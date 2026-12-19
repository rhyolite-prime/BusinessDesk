using Castle.MicroKernel.SubSystems.Conversion;
using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.ComponentModel.DataAnnotations.Schema;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace RhyolitePos.Models
{
    public class StockTransfer : Abp.Domain.Entities.Auditing.FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
    {
        public DateTime TransferDate { get; set; }
        [MaxLength(30)]
        public string BatchNo { get; set; }
        [MaxLength(30)]
        public string ReferenceNo { get; set; }
        public Guid SourceBranchId { get; set; }
        [MaxLength(100)]
        public string SourceBranchName { get; set; }
        public Guid DestinationBranchId { get; set; }
        [MaxLength(100)]
        public string DestinationBranchName { get; set; }
        [MaxLength(20)]
        public string Status { get; set; }
        [Column(TypeName = "jsonb")] public List<StockTransferDetail> StockTransferDetails { get; set; }
        public int TenantId { get; set; }

    }
}
